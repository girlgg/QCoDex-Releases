VertexOutput mapped_surface_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

MaterialAttributes evaluate_material(Surface surface) {
    const float4 packed = sample_normal_smoothness(surface.uv);
    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    const float face = surface.front_facing ? 1.0 : -1.0;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(sample_color(surface.uv).rgb);
    result.normal = normalize(normal) * face;
    result.roughness = 1.0 - packed.b;
    result.occlusion = 1.0;
    result.opacity = 1.0;
    if (params.weather_enabled != 0u) {
        const float3 source = engine_source_position(surface.world_position);
        const float3 source_normal = mul(transpose(frame.model_direction), normal);
        const float noise = sample_weather_noise(source.xz * params.weather_uv_scales.y).r;
        const float coverage = weathering_coverage(source.y, source_normal.y, noise, sample_weather_mask(surface.uv).r,
            params.weather_polynomial, params.weather_height, params.weather_coverage_range, params.weather_mask_bias);
        const float amount = coverage * params.weather_tint.a;
        const float4 overlay = sample_weather_surface(source.xz * params.weather_uv_scales.x);
        const float3 base = saturate(lerp(result.diffuse, weathering_color(overlay.r, params.weather_tint.rgb), amount));
        const float metalness = saturate(packed.a * (1.0 - amount));
        const float3 geometric = normalize(mul(transpose(frame.model_direction), surface.raw_world_normal));
        const float3 direction = weathering_normal(geometric, overlay.ba,
            0.5 * coverage * params.weather_normal_strength);
        const float normal_weight = weathering_ramp(amount, params.weather_normal_range);
        result.normal = normalize(lerp(normal, mul(frame.model_direction, direction), normal_weight)) * face;
        result.diffuse = base * (1.0 - metalness);
        result.receiver_dielectric_f0 = 0.04;
        result.f0 = lerp(result.receiver_dielectric_f0.xxx, base, metalness);
        result.receiver_source = float4(base, 1.0 + metalness);
        result.roughness = 1.0 - saturate(lerp(packed.b, overlay.g, amount));
    }
    return result;
}
