MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv * float2(8.0, 1.0);
    const float4 control = sample_cable_surface(uv);
    const float3 pigment = sample_cable_color(uv).rgb;
    const float2 xy = control.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 direction = uv_derivative_normal(
        surface.world_position, normalize(surface.raw_world_normal), surface.uv, float3(xy, z));

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(lerp(pigment, pigment * (2.0 * params.tint), control.a));
    result.normal = direction;
    result.roughness = 1.0 - saturate(params.smoothness);
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
