// requires: qcm_map_layers, qcm_map_transport
// File-selected encoded Ready or direct Burley; independent linear MFP.
SurfaceLitAttributes qcm_map_base_transport_surface(Surface s, bool expose_mfp_back_lobe) {
    uint4 words = params.l0_words;
    float2 uv = qcm_map_layer_uv(s.uv, params.l0_uv, words,
        params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0;
    float4 emission = 0.0, transport = 0.0;
    float3 ready = 0.0;
    if (qcm_map_layer_bit(words.x, 7u)) colour = sample_l0_color(uv);
    if (qcm_map_layer_bit(words.x, 8u)) normal = sample_l0_normal(uv);
    if (qcm_map_layer_bit(words.x, 12u)) tint = sample_l0_tint_mask(uv);
    if (qcm_map_layer_bit(words.x, 9u)) emission = sample_l0_emissive(uv);
    bool encoded = qcm_map_layer_bit(params.prefix_words.y, 22u);
    bool ready_active = encoded && qcm_map_layer_bit(words.x, 13u);
    bool sampled_transport = (qcm_map_layer_bit(words.x, 14u) && (!encoded || ready_active))
        || (qcm_map_layer_bit(words.x, 16u) && (!encoded || (ready_active && expose_mfp_back_lobe)));
    if (sampled_transport) transport = sample_l0_side(uv);
    if (ready_active) ready = qcm_map_ready_backlight(words, params.l0_r87, sample_l0_thin(uv).rgb, transport);
    qcm_map_layer local = qcm_map_layer_local(words, params.l0_r86, params.l0_r87,
        params.l0_r88, params.l0_r89, colour, normal, tint, emission);
    qcm_map_layer current = qcm_map_layer_source_frame(local, words, s.normal_transforms[0], 0u, 0u);
    float3 diffuse = qcm_map_material_diffuse(local);
    bool mfp_active = qcm_map_layer_bit(words.x, 16u) && (!encoded || (ready_active && expose_mfp_back_lobe));
    float3 mfp = qcm_map_material_mfp(diffuse, words, params.l0_r86, params.prefix_words, transport, mfp_active);
    float3 direct = 0.0;
    if (!encoded) direct = qcm_map_direct_burley(diffuse, mfp, words, params.l0_r87, transport);
    float z = 1.0 - 0.6000000238418579 * dot(current.xy, current.xy);
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = current.rgb; a.reflectance = current.s; a.smoothness = current.g;
    a.normal = qcm_map_layer_world_normal(s, current.xy, z, 1u, params.prefix_words);
    a.material_valid = true; a.occlusion = current.o; a.emissive = current.e;
    a.opacity = 1.0; a.coverage = 1.0;
    a.thin_back_transmission = ready; a.direct_back_transmission = direct;
    if (expose_mfp_back_lobe) a.mfp_back_lobe = float4(mfp, mfp_active ? 1.0 : 0.0);
    a.side.presence = qcm_map_layer_bit(words.y, 17u) ? 1.0 : 0.0;
    return a;
}
