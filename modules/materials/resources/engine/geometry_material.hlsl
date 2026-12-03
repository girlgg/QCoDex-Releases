// Explicit geometry inspection; no native optical behavior is implied.
float2 geometry_pixel(float3 position) {
    float4 clip = mul(frame.view_projection, float4(position, 1.0));
    float w = abs(clip.w) < 1e-6 ? (clip.w < 0.0 ? -1e-6 : 1e-6) : clip.w;
    return clip.xy / w * float2(frame.viewport.xy) * 0.5;
}
float geometry_edge_distance(float2 position, float2 a, float2 b) {
    float2 edge = b - a, relative = position - a;
    return abs(edge.x * relative.y - edge.y * relative.x) / max(length(edge), 1e-6);
}
UnlitAttributes evaluate_material(Surface s) {
    UnlitAttributes a;
    a.color = normalize(s.world_normal) * 0.5 + 0.5;
    a.opacity = 1.0;
    if (params.inspection_mode == 1u) {
        a.color = 0.8;
        if (s.triangle_available) {
            float2 p = geometry_pixel(s.world_position);
            float2 first = geometry_pixel(s.triangle_world_a);
            float2 second = geometry_pixel(s.triangle_world_b);
            float2 third = geometry_pixel(s.triangle_world_c);
            float distance = min(geometry_edge_distance(p, first, second),
                min(geometry_edge_distance(p, second, third), geometry_edge_distance(p, third, first)));
            // A 1.5-pixel ray wire. Reject face interiors at the candidate stage,
            // retaining visible and rear edges without a raster color fallback.
            a.opacity = distance <= 0.75 ? 1.0 : 0.0;
        }
    } else if (params.inspection_mode == 2u) {
        a.color = s.front_facing ? float3(.015, .12, .9) : float3(.9, .015, .025);
    } else if (params.inspection_mode == 3u) {
        const float3 normal = normalize(s.world_normal);
        const float3 light = normalize(float3(0.3, -0.4, 0.8));
        a.color = all(isfinite(normal)) ? 0.16 + 0.37 * saturate(dot(normal, light)) : 0.32;
    }
    if (params.inspection_mode == 0u || params.inspection_mode == 3u) {
        a.color = engine_map_decal_albedo(s, a.color);
        a.color += engine_inspection_baked_lighting(s);
    }
    return a;
}
