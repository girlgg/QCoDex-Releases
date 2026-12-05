// Own unit-layer film response with independently selected Ready transport.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = qcm_local_layers_evaluate(s);
    if (params.source_film_uses_authored_fresnel != 0u) {
        // The authored C8.W13 selects the fitted exponent and the Source35 channel pair.
        bool use_rg_energy = (params.prefix.w & 0x2000u) != 0u;
        a.native_film_fresnel_power = use_rg_energy ? asfloat(0x4059999au) : 5.0;
        a.native_film_uses_ba_energy = !use_rg_energy;
    }
    if ((params.l0_words.x & 0x8000u) != 0u) {
        precise float film_source = 1.0;
        if ((params.l0_words.x & 0x01000000u) == 0u) {
            qcm_F323Uv uv = qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
            film_source = sample_l0_side(uv.value).b;
            a.material_valid = a.material_valid && uv.valid && engine_l0_side_is_resident();
        }
        precise float scale = qcm_f323_half_lo(params.l0_r87.w);
        precise float bias = qcm_f323_half_hi(params.l0_r87.w);
        precise float scaled = film_source * scale;
        precise float parameter = scaled + bias;
        a.native_thin_film = film_source > 0.0 ? parameter : 0.0;
        a.material_valid = a.material_valid && qcm_f323_finite(film_source)
            && qcm_f323_finite(scale) && qcm_f323_finite(bias)
            && qcm_f323_finite(a.native_thin_film);
    }
    if (a.native_thin_film > 0.0) {
        a.material_valid = a.material_valid && engine_native_thin_film_is_resident()
            && engine_native_thin_film_has_source_mip(0u);
    }
    a.material_valid = a.material_valid && engine_native_brdf_energy_is_resident()
        && engine_native_brdf_energy_has_source_mip(0u) && a.native_lighting_profile == 4u;
    // This actual Ready back consumer is separate from the retained view/background delta.
    a.thin_back_transmission = a.transmittance;
    return a;
}
