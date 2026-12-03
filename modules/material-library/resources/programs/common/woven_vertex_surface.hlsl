// 保留原始平面选择器的 0、1 和默认分支，以及独立的细节纹理坐标。
MaterialAttributes evaluate_material(Surface surface) {
    const uint selector = uint(round(surface.color.r * 2.0));
    const float2 uv = surface.uv_layers[0];
    float4 color = 0.0;
    float4 primary = 0.0;
    uint layer = 0;
    if (selector == 0) {
        color = sample_first_color(uv);
        primary = sample_first_normal(uv);
        layer = params.detail_layers.x;
    } else if (selector == 1) {
        color = sample_second_color(uv);
        primary = sample_second_normal(uv);
        layer = params.detail_layers.y;
    }

    const float scale = layer == 2 ? 2.6 : (layer >= 3 && layer <= 7 ? 1.0 : 0.5);
    const float2 detail_uv = (surface.uv_layers[1] * 50.0) * params.detail_uv_scale * scale;
    const float2 detail = lerp(sample_detail(detail_uv, layer).rg, 0.5, primary.a);
    const float2 base_xy = primary.rg * 2.0 - 1.0;
    const float2 normal_xy = primary.rg * 2.0 - 2.0 + detail * 2.0;
    const float base_z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    const float3 tangent = surface.world_tangent.xyz;
    const float3 normal = surface.raw_world_normal;
    const float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;
    const float face = surface.front_facing ? 1.0 : -1.0;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = color.rgb;
    result.normal = normalize(tangent * normal_xy.x + bitangent * normal_xy.y + normal * (face * base_z));
    result.roughness = 1.0 - saturate(color.a);
    result.occlusion = primary.b;
    result.opacity = 1.0;
    return result;
}
