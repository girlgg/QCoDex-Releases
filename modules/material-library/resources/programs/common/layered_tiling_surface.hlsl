/** @brief 在源空间求静态放置的径向下压、局部形变和基底法线权重。 */
VertexOutput shaped_surface_vertex(VertexInput input) {
    const float3 delta = input.position - params.shape_origin;
    const float radial = saturate(2.0 - length(delta.xz) / (2.0 * params.shape_controls.x));
    const float radial2 = radial * radial;
    const float radial4 = radial2 * radial2;
    const float falloff = radial4 * (35.0 - 84.0 * radial + 70.0 * radial2) - 20.0 * radial4 * radial2 * radial;
    const float wave_offset = 0.9 * params.shape_controls.w + 0.1;
    const float edge = 1.0 - (saturate(wave_offset) - 1.0) * (saturate(wave_offset) - 1.0);
    const float2 local = delta.xz * 2.0;
    const float s = sin(delta.y);
    const float c = cos(delta.y);
    const float2 rotated = float2(c * local.x - s * local.y, s * local.x + c * local.y);
    const float waves = dot(sin(rotated * 2.0) + sin(local), float2(1.0, 1.0));
    const float level = 0.3 + 0.7 * (edge + (wave_offset - edge) * (0.1 * waves));
    const float normal_weight = smoothstep(0.5, 0.75, (1.0 + falloff * (1.0 - level)) * level);
    const float flatten = smoothstep(0.0, 1.0, level);
    const float horizontal = lerp(0.8 * (sqrt(lerp(normal_weight, level, 0.5)) - 1.0),
        2.0 * (flatten - 1.0), params.shape_controls.y);
    const float lowered = params.shape_controls.z * length(input.instance1.xyz) * (flatten - 1.0);
    const float vertical = lerp((normal_weight - 1.0) * delta.y, min(max(lowered, -delta.y), 0.0),
        params.shape_controls.y);
    input.position += float3(delta.x * horizontal, vertical, delta.z * horizontal);
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv1 *= length(input.instance0.xyz) * params.detail_scale;
    output.uv_normal1.w = normal_weight;
    return output;
}

float3 tiling_overlay(float3 base_color, float3 tint) {
    return lerp(2.0 * base_color * tint, 1.0 - 2.0 * (1.0 - base_color) * (1.0 - tint), step(0.5, base_color));
}

MaterialAttributes evaluate_material(Surface surface) {
    const float4 base = sample_base_color(surface.uv);
    const float4 packed_base = sample_base_normal(surface.uv);
    const float4 detail = sample_detail_color(surface.uv_layers[1]);
    const float2 packed_detail = sample_detail_normal(surface.uv_layers[1]).rg;
    const float3 tinted = lerp(base.rgb, tiling_overlay(base.rgb, params.base_tint), packed_base.a);
    const float3 color = lerp(tinted, tiling_overlay(tinted, detail.rgb), params.detail_amounts.x);
    const float gloss = saturate(lerp(base.a, base.a * (detail.a * 2.0), params.detail_amounts.y));

    const float weight = surface.normal_transforms[0].w;
    const float2 base_xy = float2(2.0 * packed_base.r * weight - 1.0, 2.0 * lerp(1.0, packed_base.g, weight) - 1.0);
    const float base_z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    float3 normal = -base_xy.x * surface.world_tangent.xyz - base_xy.y * surface.normal_transforms[0].xyz +
        base_z * surface.raw_world_normal;
    const float2 uv_dx = ddx_coarse(surface.uv_layers[1]);
    const float2 uv_dy = ddy_coarse(surface.uv_layers[1]);
    if (any(abs(uv_dx) > 1.0e-6) && any(abs(uv_dy) > 1.0e-6)) {
        const float3 x = cross(ddy_coarse(surface.world_position), normal);
        const float3 y = cross(normal, ddx_coarse(surface.world_position));
        const float3 tangent = x * uv_dx.x + y * uv_dy.x;
        const float3 bitangent = x * uv_dx.y + y * uv_dy.y;
        const float magnitude = max(dot(tangent, tangent), dot(bitangent, bitangent));
        if (magnitude > 0.0) {
            const float2 detail_xy = (packed_detail * 2.0 - 1.0) * params.detail_amounts.z;
            const float detail_z = sqrt(saturate(1.0 - dot(detail_xy, detail_xy)));
            normal = normal * detail_z + (bitangent * detail_xy.y - tangent * detail_xy.x) * rsqrt(magnitude);
        }
    }

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(color);
    result.f0 = 0.04;
    result.normal = normalize(normal);
    result.roughness = 1.0 - gloss;
    result.occlusion = saturate(packed_base.b);
    result.opacity = 1.0;
    return result;
}
