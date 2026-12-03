/** @brief 原始软件顶点程序使用取反的切线及同一手性生成副切线。 */
VertexOutput water_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.world_tangent.xyz = -output.world_tangent.xyz;
    output.uv_normal1.xyz = -output.uv_normal1.xyz;
    return output;
}

/** @brief 在已验证的文件页上执行水深混合和向地表的折射坐标偏移。 */
float3 water_ground_color(float3 source, float3 view, float3 detail_normal, float3 water_color) {
    float2 terrain_uv;
    const int height_page = terrain_atlas_page(source.xz, terrain_uv);
    if (height_page < 0) {
        return water_color;
    }
    const float4 height_transform = load_page_transforms(int2(1, height_page), 0);
    const float2 height_uv = source.xz * height_transform.xy + height_transform.zw;
    const float height = sample_ground_height_level(height_uv, height_page, 0.0).r * params.height_scale_bias.x
        + params.height_scale_bias.y;
    const float depth = source.y - height;
    const float depth_weight = saturate(1.0 - 1.05 * exp(-params.ground_blend.y * (depth + params.ground_blend.z)));
    const float2 shifted_position = source.xz - params.ground_sampling.w * view.xz *
        max(depth - params.ground_sampling.y, 0.0) + 8.0 * params.ground_sampling.z * detail_normal.xz;
    const int color_page = terrain_atlas_page(shifted_position, terrain_uv);
    if (color_page < 0) {
        return water_color;
    }
    const float3 ground = sample_atlas_color_level(terrain_uv, color_page, 0.0).rgb;
    return saturate(lerp(ground, water_color, depth_weight));
}

/** @brief 复现原始颜色端点、立方体掠射高光、Y 向法线和细导数粗糙度。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float time = frame.map_time.x;
    const float2 detail_uv = 4.0 * surface.uv;
    const float2 fast = sample_water_detail_bias(10.0 * surface.uv - float2(0.0, 0.025 * time), 0.0).rg;
    const float2 slow = sample_water_detail_bias(detail_uv - float2(0.0, 0.075 * time), 0.0).rg;
    const float2 overlay = sample_water_detail_bias(detail_uv - float2(0.0, 0.03 * time), 0.0).rg;
    const float4 ripple = sample_water_detail_bias(detail_uv + 0.002 * time, 0.0);
    const float2 mixed = lerp(fast, slow, 0.1);
    const float2 overlaid = select(mixed < 0.5, 2.0 * mixed * overlay, 1.0 - 2.0 * (1.0 - mixed) * (1.0 - overlay));
    const float2 xy = (mixed - 0.5 + (overlaid - mixed) * 0.1) * 0.2;
    const float up = sqrt(saturate(1.0 - dot(xy, xy)));
    const float alpha = 0.95 * ripple.a;
    const float first = alpha < 0.5 ? 2.0 * alpha * alpha : 1.0 - 2.0 * (1.0 - alpha) * (1.0 - alpha);
    const float second = first < 0.5 ? 2.0 * first * first : 1.0 - 2.0 * (1.0 - first) * (1.0 - first);
    const float attenuation = 0.6 * (1.0 - second);
    const float2 horizontal = xy * (1.0 - attenuation) * (1.0 + second);
    const float3 detail_normal = float3(horizontal.x, up + attenuation * (1.0 - up), horizontal.y);
    const float3 normal = normalize(detail_normal);
    const float3 dx = ddx_fine(normal);
    const float3 dy = ddy_fine(normal);
    const float variance = min((dot(dx, dx) + dot(dy, dy)) * asfloat(0x3e22f983u), asfloat(0x3e3851ecu));
    const float3 source = engine_source_position(surface.world_position);
    const float3 view = normalize(engine_source_position(frame.camera_exposure.xyz) - source);
    float3 reflection = view - 2.0 * dot(view, detail_normal) * detail_normal;
    reflection.y = 5.0 * reflection.y - 0.5;

    const float3 tangent_view = float3(dot(surface.view_dir, surface.world_tangent.xyz),
        dot(surface.view_dir, surface.normal_transforms[0].xyz), dot(surface.view_dir, surface.raw_world_normal));
    const float grazing = 1.0 - saturate(dot(tangent_view, detail_normal.xzy));
    const float grazing_squared = grazing * grazing;
    const float highlight = saturate(2.5 * sample_sparkle_bias(reflection, 0.0).r *
        grazing_squared * grazing_squared * grazing);
    const float3 base = asfloat(uint3(0x3d1a335a, 0x3e26faa7, 0x3e2d8e71));
    const float3 contrast = asfloat(uint3(0x3d0dd719, 0x3d726424, 0x3daa68fd));

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(base - ripple.r * contrast + highlight);
    if (params.terrain_available != 0u) {
        result.diffuse = water_ground_color(source, view, detail_normal, result.diffuse);
    }
    result.normal = normalize(mul(frame.model_direction, normal));
    result.roughness = sqrt(sqrt(saturate(variance + asfloat(0x36d1b724u))));
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
