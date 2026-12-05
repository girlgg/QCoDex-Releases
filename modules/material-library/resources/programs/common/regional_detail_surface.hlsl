/** @brief 保留原实例矩阵首行长度。ef20fd90 对 t32 的 UV 采样只使用这一长度。 */
VertexOutput regional_detail_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv_normal1.w = length(float3(input.instance0.x, input.instance1.x, input.instance2.x));
    return output;
}

MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float2 region_uv = surface.uv_layers[2];
    const float2 detail_uv = surface.uv_layers[3];
    const float4 base = sample_color_smoothness(uv);
    const float4 packed = sample_normal_metalness(uv);
    const float4 mask = sample_region_mask(region_uv);
    const float4 noise = sample_surface_noise(detail_uv * params.texture_controls.y);
    const float4 secondary = sample_detail_normals(detail_uv * params.texture_controls.x);
    const int array_layer = round(packed.b) > 0.0 ? 1 : 0;
    const float2 array_uv = uv * params.detail_uv_scale * surface.normal_transforms[0].w;
    const float4 detail = sample_detail_array(array_uv, array_layer);

    const bool upper_uv = region_uv.y >= 1.0;
    const bool right_uv = region_uv.x >= 1.0;
    const float outer_gate = upper_uv && right_uv ? 0.0 : 1.0;
    const float lower_gate = !upper_uv && right_uv ? 0.0 : 1.0;
    const float zone = region_uv.x >= 0.0 ? 1.0 : region_uv.x < -1.0
        ? (upper_uv ? params.regions.y : params.regions.x)
        : (upper_uv ? params.regions.w : params.regions.z);
    const float strength = params.surface_controls.x * zone;
    const float noise_cube = noise.g * noise.g * noise.g;
    const float mask_red = mask.r * lower_gate;
    const float mask_input = saturate(lerp(mask_red, mask_red * noise_cube, params.texture_controls.w));
    const float offset = (1.0 - strength) * 1.5;
    const float dust = weathering_curve(mask_input, saturate(float2(offset - 0.5, offset + 0.534999967)));
    const float color_scale = lerp(0.25, 1.0, noise_cube);
    float3 color = lerp(base.rgb, params.dust_color * color_scale, dust);

    const float3 source_normal = normalize(mul(transpose(frame.model_direction), surface.raw_world_normal));
    const float slope_delta = source_normal.y - 0.8;
    const float slope = saturate(slope_delta * slope_delta * slope_delta * 0.6 + 0.986666679);
    const float slope_width = params.texture_controls.z;
    const float slope_dust = noise.g * lower_gate * zone *
        weathering_ramp(slope, float2(1.0 - slope_width, 1.0)) * saturate((slope_width + 0.6) * 0.714285672);
    color = lerp(color, params.slope_dust_color * color_scale, slope_dust);

    const float region_blue = mask.b * mask.b * mask.b;
    const float wear_selector = saturate(lerp(noise.r, pow(noise.r, 0.6), region_blue));
    const float wear_input = noise.r * lerp(1.0, surface.color.a, params.surface_controls.y) >= 0.08 ? noise.a : 0.0;
    const float wear_start = 1.0 - params.surface_controls.z;
    const float wear_transition = weathering_curve(wear_input, float2(wear_start, 1.0));
    const float wear_weight = saturate((wear_input - wear_start) * 9.99999809);
    const float vertex_tint = outer_gate * (surface.color.a * 0.64 - 0.139999986);
    const float3 wore = weathering_wear_color(wear_selector, wear_transition * region_blue);
    color = lerp(color, wore * (0.5 + vertex_tint), wear_weight);

    const float edge_input = zone * lower_gate;
    const float outer_input = edge_input * mask.a;
    const float outer = params.surface_controls.w;
    const float outer_floor = 1.0 - 0.65 * outer;
    const float outer_limit = min(1.0, min(1.35 - 0.65 * outer, 1.7 - 1.105 * outer));
    const float outer_weight = weathering_curve(outer_input, float2(outer_floor, outer_limit));
    color = lerp(color, 0.638283193.xxx, outer_weight);

    const float relief = max(dust, slope_dust);
    const float detail_smoothness = saturate(base.a + (detail.b - 0.5) * params.detail_controls.y);
    const float dust_smoothness = lerp(lerp(detail_smoothness, detail_smoothness * 0.95 * noise.g, strength),
        0.1, relief);
    const float wet = noise.a - 0.35;
    const float smoothness = saturate(lerp(dust_smoothness, saturate(wet * wet * wet * 8.0) * mask.b, wear_weight));
    const float local_metalness = packed.b * (1.0 - relief) * (1.0 - wear_weight);
    const float metalness = saturate(lerp(local_metalness, 1.0, outer_weight * outer_gate));

    float2 normal_xy = packed.rg * 2.0 - 1.0;
    const float normal_z = sqrt(saturate(1.0 - dot(normal_xy, normal_xy)));
    normal_xy += (detail.rg * 2.0 - 1.0) * params.detail_controls.x;
    normal_xy += 1.5 * relief * float2(-ddx_coarse(relief), ddy_coarse(relief));
    normal_xy += (secondary.ba * 2.0 - 1.0) * (wear_transition * 0.4);
    normal_xy *= 1.0 - outer_weight;
    const float2 secondary_xy = secondary.rg * 2.0 - 1.0;
    const float secondary_z = sqrt(saturate(1.0 - dot(secondary_xy, secondary_xy)));
    const float auxiliary_detail = 0.75 * edge_input * params.detail_controls.z;
    const float outer_detail = weathering_curve(outer_input, float2(0.1, 0.3)) * (outer * 0.3);
    normal_xy += secondary_xy * max(auxiliary_detail, outer_detail);
    const float3 normal = normalize(normal_xy.x * surface.world_tangent.xyz +
        normal_xy.y * surface.normal_transforms[0].xyz + lerp(normal_z, 1.0, outer_weight) * surface.raw_world_normal);
    const float micro = saturate(lerp(1.0, max(secondary_z, max(secondary_xy.x, secondary_xy.y)), auxiliary_detail));
    const float n_dot_v = saturate(dot(normal, surface.view_dir));
    const float roughness = 1.0 - smoothness;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    const float3 base_color = saturate(color);
    result.diffuse = base_color * (1.0 - metalness);
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = lerp(result.receiver_dielectric_f0.xxx, base_color, metalness);
    result.receiver_source = float4(base_color, 1.0 + metalness);
    result.normal = normal - 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;
    result.roughness = roughness;
    result.occlusion = saturate(pow(n_dot_v + micro, exp2(-1.0 - 16.0 * roughness * roughness)) + micro - 1.0);
    result.opacity = 1.0;
    return result;
}
