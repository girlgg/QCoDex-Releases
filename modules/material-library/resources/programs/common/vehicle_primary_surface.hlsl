MaterialAttributes evaluate_material(Surface surface) {
    const float2 primary_uv = surface.uv_layers[0];
    const float2 paint_uv = (params.secondary_uv == 0u ? primary_uv : surface.uv_layers[1]) -
        float2(0.0, params.paint_v_shift);
    const float4 paint = sample_color_smoothness(paint_uv);
    float3 color = paint.rgb;
    float smoothness = paint.a;
    const float2 decal_uv = surface.uv_layers[2];
    if (params.decal_enabled != 0u && surface.color.b >= 0.75 && surface.color.b < 0.875 &&
        all(decal_uv >= 0.0) && all(decal_uv <= 1.0)) {
        const float4 decal = sample_decal(decal_uv);
        color = lerp(color, decal.rgb, decal.a);
        const float overlay = smoothness < 0.5
            ? 2.0 * smoothness * params.decal_smoothness
            : 1.0 - 2.0 * (1.0 - smoothness) * (1.0 - params.decal_smoothness);
        smoothness = lerp(smoothness, overlay, decal.a);
    }
    const float2 normal_xy = sample_normal(paint_uv).rg * 2.0 - 1.0;
    const float normal_z = sqrt(saturate(1.0 - dot(normal_xy, normal_xy)));
    float3 tangent = surface.world_tangent.xyz;
    float3 normal = surface.raw_world_normal;
    float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;
    if (params.use_posed_basis != 0u) {
        tangent = mul(surface.object_to_world, surface.normal_transforms[0].xyz);
        bitangent = mul(surface.object_to_world, surface.normal_transforms[1].xyz);
        normal = mul(surface.object_to_world, surface.normal_transforms[2].xyz);
    }

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = color;
    result.normal = normalize(tangent * normal_xy.x + bitangent * normal_xy.y + normal * normal_z);
    result.roughness = 1.0 - saturate(smoothness);
    if (params.geometry_roughness_aa != 0u) {
        const float variance = min(0.18, 0.15915494 * engine_screen_normal_variance(result.normal));
        if (variance > 0.0) {
            const float roughness_sq = result.roughness * result.roughness;
            result.roughness = sqrt(sqrt(saturate(roughness_sq * roughness_sq + variance)));
        }
    }
    result.occlusion = params.use_texture_occlusion != 0u ? sample_occlusion(primary_uv).a : 1.0;
    result.opacity = 1.0;
    return result;
}
