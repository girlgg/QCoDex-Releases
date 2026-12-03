// The original ecf6 loops own separate local normals and RGB F0. Shared
// analytic lighting retains the old offline preview's missing frame services.
struct ecf6_pair { SurfaceLitAttributes base; SurfaceLitAttributes later; float weight; bool valid; };
struct ecf6_primary_uv { float2 value; bool valid; };
SurfaceLitAttributes ecf6_attributes(Surface s, qcm_map_layer local, bool later) {
    float z = 1.0 - 0.6000000238418579 * dot(local.xy, local.xy);
    uint4 frame_words = params.prefix_words;
    // The later lobe applies the prefix12 factor twice rather than once.
    if (later) frame_words.y &= ~0x1000u;
    float3 normal = qcm_map_layer_world_normal(s, local.xy, z, 2u, frame_words);
    float metal = saturate(local.s - asfloat(0x3dcccccdu)) * asfloat(0x3f8e38e4u);
    float3 f0 = saturate(metal * local.rgb + min(local.s, asfloat(0x3dcccccdu)));
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = local.rgb; a.reflectance = local.s; a.smoothness = local.g; a.normal = normal;
    a.material_valid = true; a.occlusion = local.o; a.opacity = 1.0; a.coverage = 1.0;
    a.f0_override = float4(f0, 1.0); a.side = surface_lit_side_defaults(); return a;
}
ecf6_primary_uv ecf6_source_uv(Surface s) {
    float selector = asfloat(params.prefix_c39.x);
    float2 scale = 1.0;
    bool valid = true;
    if (selector < 0.0) {
        float magnitude = -selector;
        valid = magnitude < 4294967296.0;
        uint packed = uint(valid ? magnitude : 0.0);
        scale = float2(float(packed & 15u), float((packed >> 4u) & 15u));
    }
    ecf6_primary_uv result = {scale * s.uv, valid}; return result;
}
ecf6_pair ecf6_evaluate_pair(Surface s) {
    ecf6_primary_uv primary = ecf6_source_uv(s);
    float2 uv0 = qcm_map_layer_uv(primary.value, params.l0_uv, params.l0_words, params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    float2 uv1 = qcm_map_layer_uv(primary.value, params.l1_uv, params.l1_words, params.l1_r86, params.l1_r89, params.l1_atlas_phase);
    uint flags0 = params.l0_words.x, flags1 = params.l1_words.x;
    float4 color0 = 1.0, normal0 = 0.0, tint0 = 0.0, color1 = 1.0, normal1 = 0.0, tint1 = 0.0;
    if ((flags0 & 0x80u) != 0u) color0 = sample_l0_color(uv0);
    if ((flags0 & 0x100u) != 0u) normal0 = sample_l0_normal(uv0);
    if ((flags0 & 0x1000u) != 0u) tint0 = sample_l0_tint_mask(uv0);
    if ((flags1 & 0x80u) != 0u) color1 = sample_l1_color(uv1);
    if ((flags1 & 0x100u) != 0u) normal1 = sample_l1_normal(uv1);
    if ((flags1 & 0x1000u) != 0u) tint1 = sample_l1_tint_mask(uv1);
    qcm_map_layer base_local = qcm_map_layer_local(params.l0_words, params.l0_r86,
        uint4(0, 0, 0, 0), params.l0_r88, params.l0_r89, color0, normal0, tint0, float4(0, 0, 0, 0));
    qcm_map_layer later_local = qcm_map_layer_local(params.l1_words, params.l1_r86,
        uint4(0, 0, 0, 0), params.l1_r88, params.l1_r89, color1, normal1, tint1, float4(0, 0, 0, 0));
    // Gate uses prefix-scaled primary UV; mask uses later local UV. No COLOR,
    // height or external-weight source is added to the declared contract.
    float mask = 1.0;
    if ((flags1 & 0x400u) != 0u) mask = sample_l1_mask(uv1).r;
    float weight = qcm_map_layer_weight(float4(1, 1, 1, 1), params.l1_words.x,
        1u, sample_l1_gate(primary.value).r, mask, 0.0, params.l1_r86.w, 0u);
    ecf6_pair result = {ecf6_attributes(s, base_local, false), ecf6_attributes(s, later_local, true), weight, primary.valid};
    return result;
}
SurfaceLitAttributes evaluate_material(Surface s) { return ecf6_evaluate_pair(s).base; }
EngineFragmentOutput ecf6_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input, front_facing);
    ecf6_pair pair = ecf6_evaluate_pair(s);
    if (!pair.valid) discard;
    // Base diffuse and specular both attenuate by tau squared. Extending the
    // scalar to shared environment lighting remains an offline approximation.
    float tau = 1.0 - pair.weight, base_weight = tau * tau;
    float view_mode = frame.environment.w;
    float3 color = 0.0;
    if (view_mode >= 1.0 && view_mode <= 6.0)
        color = engine_debug(s, pair.base, view_mode) * base_weight + engine_debug(s, pair.later, view_mode) * pair.weight;
    else {
        float3 base_color = engine_shade(s, pair.base, false), later_color = engine_shade(s, pair.later, false);
        color = base_color * base_weight + later_color * pair.weight;
    }
    EngineFragmentOutput output;
    output.surface_id = engine_material_visibility();
    output.color = float4(engine_highlight(color), 1.0); output.coverage = 0xffffffffu; return output;
}
