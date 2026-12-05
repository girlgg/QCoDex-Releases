VertexOutput weathered_finish_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

MaterialAttributes evaluate_material(Surface surface) {
    // 提供方只在三个角的原始 t7 都无法采样时将预览蓝分量设为一。
    if (surface.color.b > 0.5) {
        MaterialSurfaceResponse missing = (MaterialSurfaceResponse)0;
        missing.model = 1u;
        missing.emission = float3(1.0, 0.0, 1.0);
        missing.normal = surface.world_normal;
        missing.roughness = 1.0;
        missing.occlusion = 1.0;
        missing.opacity = 1.0;
        return missing;
    }
    const float2 primary_uv = surface.uv;
    const float2 color_uv = params.use_secondary_color_uv != 0u ? surface.uv_layers[1] : primary_uv;
    const float2 region_uv = surface.uv_layers[2];
    const float2 detail_uv = surface.uv_layers[3];
    const float4 base = sample_color_smoothness(color_uv);
    const float4 packed = sample_normal_metal_occlusion(primary_uv);
    const float4 detail = sample_detail_normal(detail_uv * params.texture_controls.x);
    const float4 noise = sample_surface_noise(detail_uv * params.texture_controls.y);
    const float4 mask = sample_region_mask(region_uv);

    const bool negative_region = region_uv.x < 0.0;
    const bool far_negative_region = region_uv.x < -1.0;
    const bool upper_uv = region_uv.y >= 1.0;
    const bool outside_lower_strip = upper_uv || region_uv.x < 1.0;
    const float negative_strength = far_negative_region
        ? (upper_uv ? params.regions.y : params.regions.x)
        : (upper_uv ? params.regions.w : params.regions.z);
    const float strength = negative_region ? negative_strength : 1.0;
    const float region_gain = strength * params.surface_controls.x;
    const float noise_cube = noise.g * noise.g * noise.g;
    const float mask_red = outside_lower_strip ? mask.r : 0.0;
    const float mask_input = saturate(lerp(mask_red, mask_red * noise_cube, params.texture_controls.w));
    const float offset = (1.0 - region_gain) * 1.5;
    const float dust = weathering_curve(mask_input, saturate(float2(offset - 0.5, offset + 0.534999967)));
    const float3 dust_color = params.dust_color * lerp(0.25, 1.0, noise_cube);
    float3 color = lerp(base.rgb, dust_color, dust);

    const float3 source_basis_normal = normalize(mul(transpose(frame.model_direction), surface.raw_world_normal));
    const float slope_delta = source_basis_normal.y - 0.8;
    const float slope = saturate(slope_delta * slope_delta * slope_delta * 0.6 + 0.986666679);
    const float slope_width = params.texture_controls.z;
    const float slope_dust = outside_lower_strip ? noise.g * strength *
        weathering_ramp(slope, float2(1.0 - slope_width, 1.0)) * saturate((slope_width + 0.6) * 0.714285672) : 0.0;
    color = lerp(color, params.slope_dust_color * lerp(0.25, 1.0, noise_cube), slope_dust);

    const float region_blue_cube = mask.b * mask.b * mask.b;
    const float metal_wear_input = saturate(lerp(noise.r, pow(noise.r, 0.6), region_blue_cube));
    const float wear_height = noise.r >= 0.08 ? noise.a : 0.0;
    const float wear_start = 1.0 - params.surface_controls.z;
    const float wear_transition = weathering_curve(wear_height, float2(wear_start, 1.0));
    const float wear_layers = wear_transition * region_blue_cube;
    const float wear_weight = saturate((wear_height - wear_start) * 9.99999809);
    const float vertex_wear = upper_uv && region_uv.x >= 1.0 ? 0.0 : surface.color.r * 0.64 - 0.139999986;
    color = lerp(color, weathering_wear_color(metal_wear_input, wear_layers) * (0.5 + vertex_wear), wear_weight);

    const float relief = max(dust, slope_dust);
    const float smoothness = lerp(lerp(base.a, base.a * 0.95 * noise.g, region_gain), 0.1, relief);
    const float wet = noise.a - 0.35;
    const float coated_smoothness = lerp(smoothness, saturate(wet * wet * wet * 8.0) * mask.b, wear_weight);
    const float metalness = saturate(packed.b + surface.color.g) * (1.0 - relief) * (1.0 - wear_weight);

    float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    xy += 1.5 * relief * float2(-ddx_coarse(relief), ddy_coarse(relief));
    xy += (detail.ba * 2.0 - 1.0) * (wear_transition * 0.4);
    const float2 detail_xy = detail.rg * 2.0 - 1.0;
    const float detail_z = sqrt(saturate(1.0 - dot(detail_xy, detail_xy)));
    const float detail_weight = 0.75 * (outside_lower_strip ? strength : 0.0) * params.surface_controls.w;
    xy += detail_xy * detail_weight;
    float3 normal = normalize(xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal);
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    const float3 base_color = saturate(color);
    result.diffuse = base_color * (1.0 - metalness);
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = lerp(result.receiver_dielectric_f0.xxx, base_color, metalness);
    result.receiver_source = float4(base_color, 1.0 + metalness);
    result.normal = normal;
    result.roughness = 1.0 - saturate(coated_smoothness);
    result.occlusion = saturate(lerp(packed.a, packed.a * surface.color.r, params.surface_controls.y) *
        lerp(1.0, max(detail_z, max(detail_xy.x, detail_xy.y)), detail_weight));
    result.opacity = 1.0;
    return result;
}
