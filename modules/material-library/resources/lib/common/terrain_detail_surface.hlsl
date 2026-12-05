/** @brief 保留原始切线基底，并按放置矩阵的 X 轴长度缩放细节 UV。 */
VertexOutput terrain_detail_receiver_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv23.xy = output.uv;
    output.uv *= params.uv_scales.xy;
    output.uv1 *= length(input.instance0.xyz) * params.uv_scales.zw;
    return output;
}

float3 terrain_detail_overlay_local_color(float3 color, float3 overlay) {
    return select(color < 0.5, 2.0 * color * overlay, 1.0 - 2.0 * (1.0 - color) * (1.0 - overlay));
}

/** @brief 接收材质在地形混合前的原始局部响应。 */
struct terrain_detail_values {
    float3 color, normal;
    float smoothness, occlusion;
};

terrain_detail_values terrain_detail_surface(Surface surface, float3 dx_position, float3 dy_position) {
    const float2 detail_uv = surface.uv_layers[1];
    const float4 base = sample_base_color(surface.uv);
    const float4 packed = sample_base_normal(surface.uv);
    const float4 detail = sample_detail_color(detail_uv);
    const float4 detail_surface = sample_detail_normal(detail_uv);

    terrain_detail_values local;
    const float3 tinted = terrain_detail_overlay_local_color(base.rgb, params.base_tint);
    local.color = lerp(tinted, terrain_detail_overlay_local_color(tinted, detail.rgb), params.detail_strength.x);
    local.smoothness = lerp(base.a, 2.0 * detail.a * base.a, params.detail_strength.y);
    local.occlusion = lerp(packed.b, packed.b * detail_surface.b, params.detail_strength.w);
    const float2 base_xy = packed.rg * 2.0 - 1.0;
    const float base_z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    const float3 base_normal = base_xy.x * surface.world_tangent.xyz + base_xy.y * surface.normal_transforms[0].xyz +
        base_z * surface.raw_world_normal;
    const float2 detail_xy = (detail_surface.rg * 2.0 - 1.0) * params.detail_strength.z;
    const float detail_z = sqrt(saturate(1.0 - dot(detail_xy, detail_xy)));
    local.normal = uv_derivative_normal_from_gradients(base_normal, float3(detail_xy, detail_z),
        ddx_coarse(detail_uv), ddy_coarse(detail_uv), dx_position, dy_position, false);
    return local;
}

/** @brief 对已经完成原始混合的表面应用双面法线和视角相关遮蔽。 */
MaterialAttributes terrain_detail_response(Surface surface, terrain_detail_values detail) {
    const float facing = dot(detail.normal, surface.view_dir);
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = normalize(detail.normal - surface.view_dir * (2.0 * min(facing, 0.0)));
    response.diffuse = saturate(detail.color);
    response.roughness = 1.0 - saturate(detail.smoothness);
    const float occlusion = saturate(detail.occlusion);
    const float power = exp2(-1.0 - 16.0 * response.roughness * response.roughness);
    response.occlusion = saturate(occlusion - 1.0 + pow(saturate(dot(response.normal, surface.view_dir)) + occlusion, power));
    response.receiver_dielectric_f0 = 0.04;
    response.f0 = response.receiver_dielectric_f0;
    response.receiver_source = float4(response.diffuse, 1.0);
    response.opacity = 1.0;
    return response;
}
