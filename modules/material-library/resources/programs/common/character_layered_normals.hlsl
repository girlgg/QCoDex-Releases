MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv_layers[0];
    const uint3 region = uint3(round(sample_regions(uv).rgb));
    const uint index = region.x + region.y * 2u + region.z * 4u;
    uint layer = 0u;
    if (index < 4u) {
        layer = params.detail_layers_low[index];
    } else if (index < 8u) {
        layer = params.detail_layers_high[index - 4u];
    }
    float layer_scale = 1.0;
    if (layer == 2u) {
        layer_scale = 0.6;
    } else if (layer == 6u || layer == 7u) {
        layer_scale = 0.3;
    }
    const float2 detail_uv = surface.uv_layers[1] * (50.0 * params.detail_uv_scale * layer_scale);
    const float4 primary = sample_normal(uv);
    const float4 color = sample_color(uv);
    const float4 detail = sample_detail(detail_uv, layer);
    const float2 base_xy = primary.rg * 2.0 - 1.0;
    const float base_z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    const float2 detail_xy = detail.rg * 2.0 - 1.0;
    const float2 normal_xy = base_xy + detail_xy;
    const float3 tangent = surface.world_tangent.xyz;
    const float3 normal = surface.raw_world_normal;
    const float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = color.rgb;
    result.normal = normalize(tangent * normal_xy.x + bitangent * normal_xy.y + normal * base_z);
    // 原始局部光滑度为 t40.A 的四倍乘细节 t41 的 G 与 R。t39.B 提供 AO 的纹理分量。
    const bool use_texture_surface = params.texture_surface_scalars != 0u;
    result.roughness = use_texture_surface ? 1.0 - saturate(((4.0 * color.a) * detail.g) * detail.r) : 1.0;
    result.occlusion = use_texture_surface ? primary.b : 1.0;
    result.opacity = 1.0;
    return result;
}
