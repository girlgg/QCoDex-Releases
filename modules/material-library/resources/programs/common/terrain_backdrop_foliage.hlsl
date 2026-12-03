/** @brief 直接使用原软件顶点程序分别变换的切线、副切线与法线。 */
VertexOutput card_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    // 只在原技术按实例原点染色时消费该插值量。
    output.uv_normal1.w = frac(dot(input.instance3.xyz, float3(-542.510498046875, 125.6426010131836, 654.584228515625)));
    return output;
}

/** @brief 颜色程序使用同一几何位置执行原始深度遮罩，并显示已核验的局部表面分量。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float4 packed = sample_leaf_normal_smoothness(surface.uv);
    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy))) * (surface.front_facing ? 1.0 : -1.0);
    float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    const float4 color = sample_color(surface.uv);
    const float tint_weight = params.uniform_tint_weight != 0u ? 1.0 : color.a;
    result.diffuse = color.rgb;
    result.roughness = 1.0 - saturate(packed.a);
    result.occlusion = 1.0;
    if (params.tinted_leaf != 0u) {
        const float3 tint = params.leaf_tint.rgb + params.leaf_tint_delta * surface.normal_transforms[0].w;
        result.diffuse = saturate(lerp(color.rgb, 2.0 * color.rgb * tint, tint_weight * params.leaf_tint.a));
        result.occlusion = saturate(surface.color.a + 1.0 - params.vertex_ao_bias);
    }
    if (params.terrain_available != 0u) {
        const float3 source = engine_source_position(surface.world_position);
        float2 terrain_uv;
        const int page = terrain_atlas_page(source.xz, terrain_uv);
        if (page >= 0) {
            const float3 eye = engine_source_position(frame.camera_exposure.xyz);
            const float fade = saturate((length(eye - source) - params.terrain_distance.x) / params.terrain_distance.y);
            const float4 atlas = sample_atlas_surface_level(terrain_uv, page, 0.0);
            const float3 ground = sample_atlas_color_level(terrain_uv, page, 0.0).rgb;
            const float weight = lerp(params.terrain_color.x, params.terrain_color.y, fade) * tint_weight;
            result.diffuse = saturate(lerp(result.diffuse, ground, weight));
            result.roughness = 1.0 - saturate(lerp(packed.a, atlas.a, fade));
            result.occlusion = saturate(lerp(result.occlusion, atlas.b, fade));
            const float normal_weight = lerp(params.terrain_normal.x, params.terrain_normal.y, fade);
            if (normal_weight > 0.0) {
                const float2 xz = sample_atlas_normal_xz_level(terrain_uv, page, 0.0).rg;
                const float3 ground_normal = mul(frame.model_direction, float3(xz.x, atlas.g, xz.y) * 2.0 - 1.0);
                normal = lerp(normal, ground_normal, normal_weight);
            }
        }
    }
    if (params.volume_tint_enabled != 0u) {
        const float3 source = engine_source_position(surface.world_position);
        const float sample_value = sample_color_variation(source * 0.1).r;
        const float scale = saturate((sample_value - 0.1) * 1.25000012);
        const float weight = scale * scale * (3.0 - 2.0 * scale) * params.volume_tint_amount;
        result.diffuse = saturate(lerp(result.diffuse, params.volume_tint, weight));
    }
    normal = dot(normal, normal) > 0.0 ? normalize(normal) : normal;
    result.normal = normal - 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;
    result.opacity = sample_coverage_mask(surface.uv).r;
    if (params.depth_angular_fade > 0.0) {
        result.opacity *= saturate(abs(dot(normalize(surface.raw_world_normal), surface.view_dir)) / params.depth_angular_fade);
    } else if (params.tinted_leaf == 0u) {
        result.opacity *= saturate(abs(dot(normalize(surface.raw_world_normal), surface.view_dir)));
    }
    return result;
}
