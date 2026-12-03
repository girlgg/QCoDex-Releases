// Inspected primary frame and scalar-reflectance lighting interface.
SurfaceLitAttributes evaluate_material(Surface s) {
    float2 uv = qcm_map_layer_uv(s.uv, params.l0_uv, params.l0_words,
        params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    return qcm_map_base_response(s, uv, false, false, false);
}
