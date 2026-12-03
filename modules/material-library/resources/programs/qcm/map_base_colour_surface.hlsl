// Bounded RGB/GA/E output. Raw file layer count is neither an input nor rewritten to one.
SurfaceLitAttributes evaluate_material(Surface s) {
    uint4 words = params.l0_words;
    float4 color = 1.0, normal = float4(0.5, 0.5, 1.0, 0.5), mask = 1.0, emission = 0.0;
    if (qcm_map_nonzero_control_words(words)) {
        if (qcm_map_layer_bit(words.x, 7u) || qcm_map_layer_bit(words.x, 8u) || qcm_map_layer_bit(words.x, 9u)) {
            float2 uv = qcm_map_layer_authored_uv(s.uv, params.l0_uv, words, params.l0_r86,
                params.l0_r89, params.l0_r90, params.l0_atlas_phase);
            if (qcm_map_layer_bit(words.x, 7u)) color = sample_l0_color(uv);
            if (qcm_map_layer_bit(words.x, 8u)) normal = sample_l0_normal(uv);
            if (qcm_map_layer_bit(words.x, 7u) && qcm_map_layer_bit(words.x, 12u)) mask = sample_l0_tint_mask(uv);
            if (qcm_map_layer_bit(words.x, 9u)) emission = sample_l0_emissive(uv);
        }
    }
    return qcm_colour_surface(s, words, color, normal, mask, emission, params.color_factor,
        params.tint, params.reference, params.scale, params.normal_strength, params.emissive_color);
}
