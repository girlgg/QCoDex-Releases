// NoSceneTerrain output. Terrain VT and live scene producers remain absent.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_map_banked_layer layers[4] = {
        qcm_map_banked_layer_make(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89, params.l0_uv, params.l0_atlas_phase, params.l0_images),
        qcm_map_banked_layer_make(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89, params.l1_uv, params.l1_atlas_phase, params.l1_images),
        qcm_map_banked_layer_make(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89, params.l2_uv, params.l2_atlas_phase, params.l2_images),
        qcm_map_banked_layer_make(params.l3_words, params.l3_r86, params.l3_r87, params.l3_r88, params.l3_r89, params.l3_uv, params.l3_atlas_phase, params.l3_images)
    };
    qcm_map_layer value = qcm_map_banked_surface(s, layers, params.layer_count);
    return qcm_map_layer_surface_output(s, value, params.prefix_words, 1u, float3(0.0, 0.0, 0.0), surface_lit_side_defaults());
}
