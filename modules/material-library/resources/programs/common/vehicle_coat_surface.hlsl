/** @brief 原始顶点程序先在模型空间求副切线，再变换三个方向。 */
VertexOutput coat_surface_vertex(VertexInput input) {
    VertexOutput output = vehicle_coat_vertex(input);
    const float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    const float3 bitangent = cross(input.normal, input.tangent.xyz) * input.tangent.w;
    output.uv_normal1 = float4(normalize(mul(mul(frame.model, instance), float4(bitangent, 0.0)).xyz), 0.0);
    return output;
}

/** @brief 使用作者底漆、磨损法线及涂层光滑度生成工作台表面。 */
MaterialAttributes evaluate_material(Surface surface) {
    const vehicle_coat_response coat = vehicle_evaluate_coats(surface);
    const float2 uv = surface.uv_layers[2];
    const float3 eye = engine_source_position(frame.camera_exposure.xyz);
    const float3 position = engine_source_position(surface.world_position);
    const float close = 1.0 - saturate((length(eye - position) - 0.400000006) * 0.277777791);
    const float normal_amount = params.normal_controls.z * close * (1.0 - coat.pigment_alpha);
    const float3 flakes = sample_flake_normal(uv * params.normal_controls.x).rgb;
    float3 normal = float3(0.0, 0.0, 1.0) + (2.0 * flakes - float3(1.0, 1.0, 2.0)) * normal_amount;
    normal.xy += float2(-ddx_coarse(coat.layer_weight), ddy_coarse(coat.layer_weight)) * (1.5 * coat.layer_weight);

    const float4 weather = sample_weather_normal(uv * params.normal_controls.y);
    normal.xy += (2.0 * weather.ba - 1.0) * (0.400000006 * coat.wear_weight);
    normal = lerp(normal, float3(0.0, 0.0, 1.0), coat.top_weight);
    const float region = coat.region * coat.in_region;
    const float weather_amount = 0.75 * region * params.normal_controls.w;
    const float top_buildup = vehicle_coat_weight(region * coat.coverage.a, 0.1, 0.300000024) *
        (0.300000012 * params.upper_coat);
    const float2 weather_xy = 2.0 * weather.rg - 1.0;
    normal.xy += max(weather_amount, top_buildup) * weather_xy;

    const float pigment_smoothness = lerp(params.smoothness.x, params.smoothness.y, coat.pigment_alpha);
    const float region_smoothness = lerp(pigment_smoothness, pigment_smoothness * (0.949999988 * coat.detail.g),
        params.controls.w * coat.region);
    const float layer_smoothness = lerp(region_smoothness, 0.100000001, coat.layer_weight);
    const float wear = coat.detail.a - 0.349999994;
    const float wear_smoothness = saturate(8.0 * wear * wear * wear) * coat.coverage.b;

    const float weather_z = sqrt(saturate(1.0 - dot(weather_xy, weather_xy)));
    const float weather_occ = lerp(1.0, max(max(weather_xy.x, weather_xy.y), weather_z), weather_amount);
    const float vertex_occ = lerp(1.0, surface.color.r, params.wear_vertex_influence);

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = coat.color;
    result.normal = normalize(surface.world_tangent.xyz * normal.x + surface.normal_transforms[0].xyz * normal.y +
        surface.raw_world_normal * normal.z);
    result.roughness = 1.0 - saturate(lerp(layer_smoothness, wear_smoothness, coat.wear_blend));
    result.occlusion = saturate(vertex_occ * weather_occ);
    result.opacity = 1.0;
    return result;
}
