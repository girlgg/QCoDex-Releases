UnlitAttributes evaluate_material(Surface surface) {
    float3 d = engine_source_position(surface.world_position) - engine_source_position(frame.camera_exposure.xyz);
    float2 uv = 0.5 + 0.5 * float2(d.y - d.x, d.y + d.x) / max(dot(abs(d), 1.0), 1e-7);
    UnlitAttributes result;
    result.color = sample_atlas_level(uv, 0.0).rgb * params.radiance;
    result.opacity = 1.0;
    return result;
}
