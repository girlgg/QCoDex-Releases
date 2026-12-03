/** @brief 从同一已覆盖的地形页读取颜色、世界法线、AO 与光滑度。 */
void terrain_atlas_sample(float2 uv, out float3 color, out float3 normal, out float ao, out float roughness) {
    const float4 packed = sample_atlas_surface(uv);
    const float2 normal_xz = sample_atlas_normal_xz(uv).rg;
    color = sample_atlas_color(uv).rgb;
    normal = normalize(float3(normal_xz.x, packed.g, normal_xz.y) * 2.0 - 1.0);
    ao = packed.b;
    roughness = 1.0 - packed.a;
}
