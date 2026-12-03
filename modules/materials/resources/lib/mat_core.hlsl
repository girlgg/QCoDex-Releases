// Generic material helpers. Matrices represent columns in the public ABI.
bool mat_finite4(float4 value) { return all((asuint(value) & 0x7f800000u) != 0x7f800000u); }
float mat_channel(float4 value, uint index) {
    switch (index) { case 0u: return value.r; case 1u: return value.g; case 2u: return value.b; default: return value.a; }
}
float3x3 mat_tangent_frame(Surface s) {
    float3 n = s.world_normal;
    float3 candidate = s.world_tangent.xyz - n * dot(n, s.world_tangent.xyz);
    float length_t = length(candidate);
    float3 t = length_t > 0.000001 ? candidate / max(length_t, 0.000001) : float3(1.0, 0.0, 0.0);
    float3 b = normalize(cross(n, t) * (s.world_tangent.w < 0.0 ? -1.0 : 1.0));
    return engine_columns3(t, b, n);
}
float3 mat_normal_rgb(float4 sampled) { return normalize(sampled.xyz * 2.0 - 1.0); }
float3 mat_normal_octahedral(float2 encoded, bool flip_y) {
    float2 p = encoded * 2.0 - 1.0; if (flip_y) p.y = -p.y;
    float3 n = float3(p, 1.0 - abs(p.x) - abs(p.y));
    if (n.z < 0.0) n = float3((1.0 - abs(n.yx)) * sign(n.xy), n.z);
    return normalize(n);
}
float3 mat_apply_normal(Surface s, float3 local, float strength) { return normalize(lerp(s.world_normal, mul(mat_tangent_frame(s), local), strength)); }
float3 mat_blend_mix(float3 base, float3 layer, float opacity) { return lerp(base, layer, saturate(opacity)); }
float3 mat_blend_multiply(float3 base, float3 layer, float opacity) { return lerp(base, base * layer, saturate(opacity)); }
float3 mat_blend_add(float3 base, float3 layer, float opacity) { return lerp(base, base + layer, saturate(opacity)); }
float3 mat_blend_overlay(float3 base, float3 layer, float opacity) {
    float3 overlay = select(base >= 0.5, 1.0 - 2.0 * (1.0 - base) * (1.0 - layer), 2.0 * base * layer);
    return lerp(base, overlay, saturate(opacity));
}
float mat_ue_specular_to_f0(float specular) { return 0.08 * specular; }
