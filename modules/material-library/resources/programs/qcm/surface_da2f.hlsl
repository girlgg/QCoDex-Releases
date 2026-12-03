// Exact current da2f/5874 source-local unit branch. All source27 weights are
// genuine frozen geometry inputs; no authored/default/native-frame substitute.
SurfaceDa2fAttributes evaluate_material(Surface s) {
    SurfaceDa2fAttributes a = (SurfaceDa2fAttributes)0;
    if (!engine_source_record_validated() || params.layer_count != 1u || params.source_native_lighting_profile != 1u ||
        params.source_rgb_reflectance != 1u || any(params.prefix != uint4(0x20040080u, 0x4026u, 0x90021fc2u, 3u)) ||
        params.words.x != 0x0f0141c0u || params.words.y != 0x1000u) {
        return a;
    }
    // This finite source branch has angle0=0 and scroll/spin=0. Their zero
    // products are specialized, not a native current-time value guessed as0.
    if ((params.words.z >> 22u) != 0u || params.r89.z != 0u || (params.r89.y >> 16u) != 0u ||
        (params.r86.x >> 16u) != 0x0101u) {
        return a;
    }
    float2 offset = float2(f16tof32(params.words.w & 65535u), f16tof32(params.words.w >> 16u));
    float2 scale = float2(f16tof32((params.words.z << 4u) & 32752u), f16tof32((params.words.z >> 7u) & 32752u));
    float2 centring = float2(f16tof32(params.r89.w & 65535u), f16tof32(params.r89.w >> 16u));
    float2 uv = ((s.uv - 0.5) * centring + 0.5) * scale + offset;
    if (!qcm_character_finite2(uv) || any(scale <= 0.0)) {
        return a;
    }
    qcm_Da2fAtlasPlan plan = qcm_da2f_atlas_plan(uv, s.material_values[0]);
    if (!plan.valid) {
        return a;
    }
    bool resident = engine_color_is_resident() && engine_normal_is_resident() && engine_mfp_is_resident() &&
        engine_native_brdf_energy_is_resident();
    if (!resident) {
        return a;
    }
    float4 atlas_samples[4] = {
        float4(0.0, 0.0, 0.0, 0.0), float4(0.0, 0.0, 0.0, 0.0), float4(0.0, 0.0, 0.0, 0.0), float4(0.0, 0.0, 0.0, 0.0)};
    if (plan.enabled) {
        if (!engine_atlas_normal_is_resident()) {
            return a;
        }
        for (uint cell = 0u; cell < 4u; ++cell) {
            atlas_samples[cell] = sample_atlas_normal(plan.uv[cell]);
        }
    }
    float4 color = sample_color(uv), normal = sample_normal(uv), mfp = sample_mfp(uv);
    float thickness_scale = f16tof32((params.r87.z << 4u) & 32752u);
    a.local = qcm_da2f_material_current(color,
        normal,
        params.r88.x,
        params.r86.x,
        params.r86.y,
        params.r86.z,
        float4(1.0, 0.0, 0.0, 1.0),
        plan,
        atlas_samples,
        mfp,
        (params.r86.z >> 16u) & 255u,
        thickness_scale);
    qcm_CharacterNormal world = qcm_character_normal_frame(s.raw_world_normal,
        s.world_tangent.xyz,
        s.world_tangent.w,
        s.front_facing,
        params.prefix.y,
        a.local.layer.normal_xy);
    a.normal = world.value;
    a.roughness = da2f_raster_roughness(s, a.local.layer.smoothness_g);
    a.material_valid =
        resident && a.local.valid && world.computed == 1u && world.issues == 0u && qcm_character_finite(a.roughness);
    return a;
}
/** @brief 已求值原生四权重的现有几何通道；不是私有 u32 索引的浮点转换。 */
struct Da2fSourceInput {
    [[vk::location(19)]] float4 weights : TEXCOORD12;
};
struct Da2fVertexOutput {
    VertexOutput geometry;
    [[vk::location(16)]] sample float4 weights : TEXCOORD15;
};
Da2fVertexOutput da2f_vertex(VertexInput input, Da2fSourceInput source) {
    Da2fVertexOutput output;
    output.geometry = engine_vertex_values(input);
    output.weights = source.weights;
    return output;
}
EngineFragmentOutput da2f_fragment(
    Da2fVertexOutput input, bool front : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface_at_sample(input.geometry, front, sample_index);
    s.material_values[0] = input.weights;
    return engine_fragment(s);
}
