// 局部透射使用发布版 TransparentDepth 的 Target1。雨量动画由原生帧状态驱动，
// 此处求值静态检查分支。几何原点高度来自软件顶点 t1 的未变形位置。
NativeScopeColourAttributes evaluate_material(Surface surface) {
    float2 base_uv = surface.uv;
    float2 detail_uv = surface.uv_layers[1];
    float3 normal = normalize(surface.raw_world_normal);

    // 原着色器在源世界空间中构造导数基。统一到源坐标后，视口轴转换不会改变法线方向。
    float3 axis_x = normalize(engine_column4(frame.model, 0).xyz);
    float3 axis_y = normalize(engine_column4(frame.model, 1).xyz);
    float3 axis_z = normalize(engine_column4(frame.model, 2).xyz);
    float3 source_normal = float3(dot(normal, axis_x), dot(normal, axis_y), dot(normal, axis_z));
    float3 source_view = float3(dot(surface.view_dir, axis_x), dot(surface.view_dir, axis_y), dot(surface.view_dir, axis_z));
    float3 position = engine_source_position(surface.world_position);

    float3 damage = sample_damage_normal(detail_uv * params.damage_scale).rgb;
    bool damaged = params.damage_enabled != 0;
    float3 deformed = damaged ? damage : float3(0.5, 0.5, 1.0);
    float4 rain = sample_rain_normal(detail_uv * (32.0 * params.rain_scale));
    float local_height = surface.uv_layers[2].x;
    float height_factor = saturate((max(local_height, 0.0) + 0.1 + params.height_offset - params.height_bias) * 10.0);
    float height_fade = height_factor * height_factor * (3.0 - 2.0 * height_factor);
    float rain_presence = step(1.01 - 0.25 * saturate(1.0 - height_fade), rain.b);
    float rain_weight = rain_presence * saturate(rain.a * 1.2 - 0.1) * (1.0 - abs(clamp(source_normal.y, -1.0, 0.0)));
    float3 encoded_normal = lerp(lerp(deformed, rain.rgb, rain_weight), float3(0.5, 0.5, 1.0), asfloat(0x3f1e76c9u));
    float3 adjusted = uv_derivative_normal(position, source_normal, detail_uv, encoded_normal * 2.0 - 1.0);

    float reflectance_mask = max(sample_surface_mask(base_uv * params.surface_scale).g * 0.125, sample_local_mask(base_uv).r);
    reflectance_mask = max(reflectance_mask, damaged ? damage.b : 0.0);
    float f0 = max(0.04, saturate(reflectance_mask));
    float grazing = 1.0 - abs(dot(source_view, adjusted));
    float grazing_squared = grazing * grazing;
    float transmission = 1.0 - (f0 + (1.0 - f0) * grazing_squared * grazing_squared * grazing);
    float3 center_tint = params.use_vertex_tint != 0 ? surface.color.rgb : params.center_tint;
    float3 tint = lerp(params.edge_tint, center_tint, saturate(dot(source_view, source_normal)));

    NativeScopeColourAttributes result;
    result.coefficient = saturate(transmission * saturate(tint));
    return result;
}
