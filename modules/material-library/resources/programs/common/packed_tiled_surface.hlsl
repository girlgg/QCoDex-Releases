/** @brief 从原始放置的 X 列得到细节 UV 比例，保留局部顶点本身的基础 UV。 */
VertexOutput tiled_detail_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv1 = output.uv * length(input.instance0.xyz) * params.tile_scale;
    return output;
}

/** @brief 根据金属度采样原始细节层，并还原局部颜色、镜面和法线输入。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float4 base_fields = sample_base_normal(surface.uv);
    const float4 base = sample_base_color(surface.uv);
    const bool uses_region = params.use_region_palette != 0u;
    float metalness = saturate(params.constant_metalness >= 0.0 ? params.constant_metalness : base_fields.b);
    const uint nonmetal_layer = uses_region ? uint(round(saturate(surface.color.a) * 7.0)) : params.nonmetal_detail_layer;
    // 原始 round_ne 在 0.5 处选择非金属分支。
    const uint layer = metalness > 0.5 ? params.metal_detail_layer : nonmetal_layer;
    const float4 detail = sample_detail(surface.uv_layers[1], layer);
    float3 color = base.rgb;
    if (params.local_color_decal_tint.a > 0.0) {
        color = lerp(color, color * params.local_color_decal_tint.rgb, (1.0 - base_fields.b) * base_fields.a);
        const float2 decal_uv = surface.uv_layers[2];
        if (all(floor(decal_uv) == 0.0)) {
            const float4 decal = sample_local_color_decal(decal_uv);
            color = lerp(color, decal.rgb, decal.a);
        }
    }
    float layer_weight = 0.0;
    if (params.color_overlay_controls.y > 0.0) {
        const float4 overlay = sample_color_overlay(surface.uv * params.color_overlay_controls.x);
        layer_weight = params.color_overlay_controls.y * overlay.a;
        color = lerp(color, overlay.rgb, layer_weight);
    }
    const float tint_alpha = params.tint_uses_packed_alpha != 0u ? base_fields.a : 1.0;
    const float tint_weight = (1.0 - metalness) * (1.0 - layer_weight) * tint_alpha;
    const float3 tint = uses_region ? surface.color.rgb : params.tint;
    float3 base_color = saturate(lerp(color, 2.0 * color * tint, tint_weight));
    const float lower = clamp(params.gloss_and_normal.x, 0.0001, 1.0);
    const float upper = max(lower, saturate(params.gloss_and_normal.y));
    const float base_gloss = saturate(lower + (upper - lower) * base.a + (detail.b - 0.5) * params.gloss_and_normal.w);
    float gloss = lerp(base_gloss, base_gloss * params.color_overlay_controls.z, layer_weight);
    const float2 base_xy = base_fields.rg * 2.0 - 1.0;
    const float2 xy = base_xy + (detail.rg * 2.0 - 1.0) * params.gloss_and_normal.z;
    const float z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    if (params.flip_backface_normals != 0u && !surface.front_facing) {
        normal = -normal;
    }
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;
    if (params.weather_enabled != 0u) {
        const float3 source = engine_source_position(surface.world_position);
        const float height = params.weather_instance_relative_height != 0u ? source.y - surface.source_instance_y : source.y;
        // 该原排列的 t7 与 t4 共享 UV，b396 和 b416 控制高度和噪声门控。
        const float2 mask_uv = surface.uv;
        const float2 projected_uv = params.weather_use_mask_uv_projection != 0u ? mask_uv : source.xz;
        const float3 source_normal = mul(transpose(frame.model_direction), normal);
        const float noise = sample_weather_noise(projected_uv * params.weather_uv_scales.y).r;
        const float nearby = weathering_near_height(height, params.weather_height.x);
        const float coverage = weathering_coverage(height, source_normal.y, noise,
            sample_weather_mask(mask_uv).r, params.weather_polynomial, params.weather_height,
            params.weather_coverage_range, params.weather_mask_bias + nearby);
        const float amount = coverage * params.weather_tint.a;
        const float4 weather = sample_weather_surface(projected_uv * params.weather_uv_scales.x);
        base_color = lerp(base_color, weathering_color(weather.r, params.weather_tint.rgb), amount);
        gloss = lerp(gloss, weather.g, amount);
        metalness *= 1.0 - amount;
        const float3 geometric = normalize(mul(transpose(frame.model_direction), surface.raw_world_normal));
        const float3 weather_normal = weathering_normal(geometric, weather.ba, coverage * 0.5 * params.weather_normal_strength);
        normal = lerp(normal, mul(frame.model_direction, weather_normal), weathering_ramp(amount, params.weather_normal_range));
    }

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = base_color * (1.0 - metalness);
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = lerp(result.receiver_dielectric_f0.xxx, base_color, metalness);
    if (params.receiver_source_enabled != 0u) {
        result.receiver_source = float4(base_color, 1.0 + metalness);
    }
    result.normal = normalize(normal);
    result.roughness = 1.0 - gloss;
    result.occlusion = params.packed_occlusion != 0u ? base_fields.b : 1.0;
    result.opacity = 1.0;
    return result;
}
