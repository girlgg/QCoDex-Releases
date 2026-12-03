// Original ordinal coordinates, raw-primary gate and EXEC13 loop.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_map_layer accumulated = qcm_map_layer_make(float3(0, 0, 0), 0.0, 0.0, float2(0, 0), 0.0, float3(0, 0, 0));
    if (params.ordinal_layer_count > 0u && qcm_map_layer_active(params.l0_words)) {
        qcm_map_six_demand demand = qcm_map_layer_six_demand(params.l0_words, 0u);
        float2 uv = 0.0;
        if (demand.colour || demand.normal || demand.tint || demand.emission)
            uv = qcm_map_layer_split_local_uv(s.uv_layers[0], params.l0_uv, params.l0_words, params.l0_r86, params.l0_r89, params.l0_atlas_phase);
        float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0, emission = 0.0;
        if (demand.colour) colour = sample_l0_color(uv);
        if (demand.normal) normal = sample_l0_normal(uv);
        if (demand.tint) tint = sample_l0_tint_mask(uv);
        if (demand.emission) emission = sample_l0_emissive(uv);
        qcm_map_layer local = qcm_map_layer_local(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89, colour, normal, tint, emission);
        accumulated = local;
    }
    if (params.ordinal_layer_count > 1u && qcm_map_layer_active(params.l1_words)) {
        qcm_map_six_demand demand = qcm_map_layer_six_demand(params.l1_words, 1u);
        float2 uv = 0.0;
        if (demand.colour || demand.normal || demand.tint || demand.emission || (demand.weight && (qcm_map_layer_bit(params.l1_words.x, 10u) || (qcm_map_layer_bit(params.l1_words.x, 11u) && !qcm_map_layer_bit(params.l1_words.y, 6u)))))
            uv = qcm_map_layer_split_local_uv(s.uv_layers[1], params.l1_uv, params.l1_words, params.l1_r86, params.l1_r89, params.l1_atlas_phase);
        float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0, emission = 0.0;
        if (demand.colour) colour = sample_l1_color(uv);
        if (demand.normal) normal = sample_l1_normal(uv);
        if (demand.tint) tint = sample_l1_tint_mask(uv);
        if (demand.emission) emission = sample_l1_emissive(uv);
        qcm_map_layer local = qcm_map_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89, colour, normal, tint, emission);
        if (demand.weight) {
            float mask = 1.0, height = 1.0;
            if (qcm_map_layer_bit(params.l1_words.x, 10u)) mask = sample_l1_mask(uv).r;
            if (qcm_map_layer_bit(params.l1_words.x, 11u)) height = sample_l1_height(qcm_map_layer_split_height_uv(s.uv_layers[1], uv, params.l1_words, params.l1_r90)).r;
            float weight = qcm_map_layer_split_height_weight(s.color, params.l1_words, 1u, sample_l1_gate(s.uv_layers[0]).r, mask, height, params.l1_r86.w, params.l1_r90);
            qcm_map_layer framed = local;
            if (demand.frame) {
                float4 transform = s.normal_transforms[0];
                framed = qcm_map_layer_make(local.rgb, local.s, local.g,
                    float2(dot(local.xy, transform.xy), dot(local.xy, transform.zw)), local.o, local.e);
            }
            if (weight >= 0.003921568859368563) accumulated = qcm_map_layer_six_blend(accumulated, framed, params.l1_words.x, weight);
        }
    }
    if (params.ordinal_layer_count > 2u && qcm_map_layer_active(params.l2_words)) {
        qcm_map_six_demand demand = qcm_map_layer_six_demand(params.l2_words, 2u);
        float2 uv = 0.0;
        if (demand.colour || demand.normal || demand.tint || demand.emission || (demand.weight && (qcm_map_layer_bit(params.l2_words.x, 10u) || (qcm_map_layer_bit(params.l2_words.x, 11u) && !qcm_map_layer_bit(params.l2_words.y, 6u)))))
            uv = qcm_map_layer_split_local_uv(s.uv_layers[2], params.l2_uv, params.l2_words, params.l2_r86, params.l2_r89, params.l2_atlas_phase);
        float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0, emission = 0.0;
        if (demand.colour) colour = sample_l2_color(uv);
        if (demand.normal) normal = sample_l2_normal(uv);
        if (demand.tint) tint = sample_l2_tint_mask(uv);
        if (demand.emission) emission = sample_l2_emissive(uv);
        qcm_map_layer local = qcm_map_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89, colour, normal, tint, emission);
        if (demand.weight) {
            float mask = 1.0, height = 1.0;
            if (qcm_map_layer_bit(params.l2_words.x, 10u)) mask = sample_l2_mask(uv).r;
            if (qcm_map_layer_bit(params.l2_words.x, 11u)) height = sample_l2_height(qcm_map_layer_split_height_uv(s.uv_layers[2], uv, params.l2_words, params.l2_r90)).r;
            float weight = qcm_map_layer_split_height_weight(s.color, params.l2_words, 2u, sample_l2_gate(s.uv_layers[0]).r, mask, height, params.l2_r86.w, params.l2_r90);
            qcm_map_layer framed = local;
            if (demand.frame) {
                float4 transform = s.normal_transforms[1];
                framed = qcm_map_layer_make(local.rgb, local.s, local.g,
                    float2(dot(local.xy, transform.xy), dot(local.xy, transform.zw)), local.o, local.e);
            }
            if (weight >= 0.003921568859368563) accumulated = qcm_map_layer_six_blend(accumulated, framed, params.l2_words.x, weight);
        }
    }
    return qcm_map_layer_surface_output(s, accumulated, params.prefix_words, 1u, float3(0, 0, 0), surface_lit_side_defaults());
}
