// requires: qcm_map_layers, qcm_map_transport
// Common local six, Ready/Direct, MFP and numeric Side output operations.
SurfaceLitAttributes qcm_map_base_response(Surface s, float2 uv, bool raw_source_frame, bool angular_diffuse, bool rgb_f0) {
    uint4 words = params.l0_words;
    float4 colour = 1.0, normal = float4(0.0, 0.5, 1.0, 0.5), tint = 1.0;
    float4 emission = 0.0, transport = 0.0;
    float3 ready = 0.0;
    if (qcm_map_layer_bit(words.x, 7u)) colour = sample_l0_color(uv);
    if (qcm_map_layer_bit(words.x, 8u)) normal = sample_l0_normal(uv);
    if (qcm_map_layer_bit(words.x, 12u)) tint = sample_l0_tint_mask(uv);
    if (qcm_map_layer_bit(words.x, 9u)) emission = sample_l0_emissive(uv);
    bool encoded = qcm_map_layer_bit(params.prefix_words.y, 22u);
    bool ready_live = encoded && qcm_map_layer_bit(words.x, 13u);
    bool mfp_live = qcm_map_layer_bit(words.x, 16u) && (!encoded || ready_live);
    bool side_sampled = (qcm_map_layer_bit(words.x, 17u) || qcm_map_layer_bit(words.x, 18u))
        && !qcm_map_layer_bit(words.x, 24u);
    bool transport_sampled = (qcm_map_layer_bit(words.x, 14u) && (!encoded || ready_live)) || mfp_live || side_sampled;
    if (transport_sampled) transport = sample_l0_side(uv);
    if (ready_live) ready = qcm_map_prefix_selected_ready(words, params.l0_r87, params.prefix_words,
        sample_l0_thin(uv), transport);
    qcm_map_layer local = qcm_map_layer_local(words, params.l0_r86, params.l0_r87,
        params.l0_r88, params.l0_r89, colour, normal, tint, emission);
    qcm_map_layer current = qcm_map_layer_source_frame(local, words, s.normal_transforms[0], 0u, 0u);
    float3 diffuse = qcm_map_material_diffuse(local);
    float3 mfp = qcm_map_material_mfp(diffuse, words, params.l0_r86, params.prefix_words, transport, mfp_live);
    float3 direct = 0.0;
    if (!encoded) direct = qcm_map_direct_burley(diffuse, mfp, words, params.l0_r87, transport);
    SurfaceLitSide side = qcm_map_layer_side_local(local.rgb, words, params.l0_r86,
        params.l0_r87, params.l0_r90, params.l0_r93, transport, 0u);
    side.angular_diffuse_enabled = angular_diffuse;
    float z = 1.0 - 0.6000000238418579 * dot(current.xy, current.xy);
    float3 world_normal = qcm_map_layer_world_normal(s, current.xy, z, 1u, params.prefix_words);
    if (raw_source_frame) world_normal = qcm_map_raw_source_normal(s, current.xy, z, params.prefix_words);
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = current.rgb; a.reflectance = current.s; a.smoothness = current.g;
    a.normal = world_normal; a.material_valid = true; a.occlusion = current.o; a.emissive = current.e;
    a.opacity = 1.0; a.coverage = 1.0;
    a.thin_back_transmission = ready; a.direct_back_transmission = direct;
    // Direct consumes MFP in its RGB conversion. Encoded Ready alone exposes the independent light shape.
    if (encoded && ready_live && mfp_live) a.mfp_back_lobe = float4(mfp, 1.0);
    if (rgb_f0) {
        float metal = saturate(current.s - 0.10000000149011612) * asfloat(0x3f8e38e4u);
        a.f0_override = float4(saturate(metal * current.rgb + min(current.s, 0.10000000149011612)), 1.0);
    }
    a.side = side; return a;
}
