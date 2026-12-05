/** @brief 按原始实例原点计算法线扰动所用的源单位相机距离。 */
VertexOutput window_mask_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    const float3 origin = mul(frame.model, input.instance3).xyz;
    output.uv_normal2.w = distance(engine_source_position(frame.camera_exposure.xyz), engine_source_position(origin));
    return output;
}

/** @brief 重放两条原始透明技术共用的局部无色透射系数。 */
NativeScopeColourAttributes evaluate_material(Surface surface) {
    // t4、t5 按网格原声明取样。两张原始蒙版的 R/G 分量分别相乘。
    const float2 first_mask = sample_pair_mask(surface.uv).rg;
    const float2 second_mask = params.independent_mask != 0u ? sample_secondary_mask(surface.uv_layers[1]).rg : first_mask;
    const float mask_weight = saturate(dot(first_mask, second_mask) * (0.2 * params.mask_scale));
    const float f0 = saturate(params.reflectance + params.reflectance_scale * mask_weight);
    const float2 xy = float2(surface.uv.x - 0.5, 0.5 - surface.uv.y);
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float amount = (0.5 - 0.45 * saturate(surface.normal_transforms[1].w * 0.1)) * params.normal_strength;
    const float3 tangent = surface.world_tangent.xyz;
    const float3 bitangent = surface.normal_transforms[0].xyz;
    const float3 geometric_normal = surface.raw_world_normal;
    float3 normal = geometric_normal * (1.0 + amount * (z - 1.0)) - amount * (xy.x * tangent + xy.y * bitangent);
    if (params.light_bend != 0.0 && frame.light_count.x != 0u) {
        const LightGpu light = lights[0];
        if (light.source.w == 0.0) {
            // 原 PS 将 OutdoorLight 反射方向和视线的差投影回同一切线基。
            const float3 reflected = reflect(-normalize(light.source.xyz), normalize(normal));
            const float bend_weight = params.light_bend * saturate(dot(surface.view_dir, reflected));
            const float3 bend = (reflected - surface.view_dir) * bend_weight;
            const float face = surface.front_facing ? 1.0 : -1.0;
            normal += face * (tangent * dot(tangent, bend) + bitangent * dot(bitangent, bend) +
                geometric_normal * dot(geometric_normal, bend));
        }
    }
    const float grazing = 1.0 - abs(dot(surface.view_dir, normalize(normal)));
    const float grazing_squared = grazing * grazing;
    const float reflected = f0 + (1.0 - f0) * grazing_squared * grazing_squared * grazing;
    NativeScopeColourAttributes result;
    result.coefficient = saturate(1.0 - reflected).xxx;
    return result;
}
