// Source-qualified native unit emission, shared by raster and ray.
// This programme declares R73; the shared library does not sample that image.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a=surface_lit_defaults(s);
    a.material_valid=false;
    if (!engine_source_record_validated() || params.layer_count != 1u
        || (params.l0_words.y & 0x1000u) == 0u) { return a; }
    qcm_F323Uv uv=qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
    if (!uv.valid) { return a; }
    qcm_LocalUnitEmission emission={float3(0.0,0.0,0.0),uv.valid};
    if ((params.l0_words.x & 512u) != 0u) {
        float3 emission_sample=sample_l0_emission(uv.value).rgb;
        emission=qcm_local_unit_emission(params.l0_words.x,params.l0_r87.y,
            params.emissive_bit20_scale,params.emissive_scale,emission_sample,uv.valid,
            engine_l0_emission_is_resident());
    }
    a=qcm_local_layers_evaluate(s,false,emission.value);
    a.material_valid=a.material_valid&&emission.valid;
    return a;
}
